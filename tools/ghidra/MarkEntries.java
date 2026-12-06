import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import java.util.ArrayDeque;
import java.util.HashSet;

/**
 * Marks the cartridge entries, then dumps the inventory.
 *
 * <p>The auto-analyzer never enters the cart: no entry point is defined
 * at $10000, so only the BIOS side gets functions. This script
 * disassembles each handler slot, follows its JMP, and creates a
 * function at every reached target before printing the inventory.
 */
public class MarkEntries extends GhidraScript {
    Address addr(long off) {
        return currentProgram.getAddressFactory()
                .getDefaultAddressSpace().getAddress(off);
    }

    String hex(long off) {
        return String.format("%08X", off);
    }

    String bytesHex(Address a, int n) {
        try {
            byte[] b = new byte[n];
            currentProgram.getMemory().getBytes(a, b);
            StringBuilder sb = new StringBuilder();
            for (byte x : b) {
                sb.append(String.format("%02X", x));
            }
            return sb.toString();
        }
        catch (Exception e) {
            return "ERR";
        }
    }

    void funcAt(Address t) throws Exception {
        if (currentProgram.getFunctionManager().getFunctionAt(t) != null) {
            return;
        }
        Function f = createFunction(t, null);
        println("ENTRY " + t + (f == null ? " NOFUNC" : " " + f.getName()));
    }

    boolean inCart(Address a) {
        long off = a.getOffset();
        return off >= 0x10000L && off < 0x30000L;
    }

    void walk(Instruction first) throws Exception {
        HashSet<Address> seen = new HashSet<Address>();
        ArrayDeque<Instruction> work = new ArrayDeque<Instruction>();
        work.add(first);
        int steps = 0;
        while (!work.isEmpty() && steps < 200000) {
            Instruction ins = work.removeFirst();
            steps++;
            for (Address t : ins.getFlows()) {
                if (!inCart(t) || !seen.add(t)) {
                    continue;
                }
                disassemble(t);
                Instruction next =
                        currentProgram.getListing().getInstructionAt(t);
                if (next == null) {
                    println("NODIS " + t);
                    continue;
                }
                try {
                    funcAt(t);
                }
                catch (Exception e) {
                    println("NOFUNC " + t + " " + e.getMessage());
                }
                work.add(next);
            }
        }
        println("WALKSTEPS=" + steps);
    }

    @Override
    public void run() throws Exception {
        long[] slots = {0x10000L, 0x10006L, 0x1000CL, 0x10012L,
                0x10018L, 0x1001EL, 0x10024L, 0x100A8L, 0x10116L};
        for (long s : slots) {
            Address a = addr(s);
            println("BEFORE " + hex(s) + " unit="
                    + currentProgram.getListing().getCodeUnitAt(a)
                    + " bytes=" + bytesHex(a, 6));
            Instruction ins = currentProgram.getListing().getInstructionAt(a);
            if (ins == null) {
                clearListing(a);
                disassemble(a);
                ins = currentProgram.getListing().getInstructionAt(a);
            }
            if (ins == null) {
                println("NODIS " + hex(s));
                continue;
            }
            println("SLOT " + hex(s) + " -> " + ins);
            try {
                funcAt(a);
            }
            catch (Exception e) {
                println("NOFUNC " + a + " " + e.getMessage());
            }
            walk(ins);
        }
        FunctionIterator it =
                currentProgram.getFunctionManager().getFunctions(true);
        int n = 0;
        int carts = 0;
        while (it.hasNext()) {
            Function f = it.next();
            if (f.getEntryPoint().getOffset() >= 0x10000L) {
                carts++;
                if (carts <= 500) {
                    println("CARTFUNC " + f.getEntryPoint() + " "
                            + f.getName());
                }
            }
            n++;
        }
        println("CARTCOUNT=" + carts);
        println("FUNCCOUNT=" + n);
    }
}
