import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;

/** Inventory dump for the Sisyphus headless import check. */
public class DumpInventory extends GhidraScript {
    @Override
    public void run() throws Exception {
        println("IMAGEBASE=" + currentProgram.getImageBase());
        println("LANG=" + currentProgram.getLanguage().getLanguageID());
        long[] probes = {0x10000L, 0x100A8L, 0x10006L, 0x10080L};
        for (long off : probes) {
            Address a = currentProgram.getAddressFactory()
                    .getDefaultAddressSpace().getAddress(off);
            Instruction ins = currentProgram.getListing().getInstructionAt(a);
            println(String.format("PROBE %08X -> %s",
                    off, ins == null ? "null" : ins.toString()));
        }
        FunctionIterator it =
                currentProgram.getFunctionManager().getFunctions(true);
        int n = 0;
        while (it.hasNext()) {
            Function f = it.next();
            if (n < 120) {
                println("FUNC " + f.getEntryPoint() + " " + f.getName());
            }
            n++;
        }
        println("FUNCCOUNT=" + n);
    }
}
