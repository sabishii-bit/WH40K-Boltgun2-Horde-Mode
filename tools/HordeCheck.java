// Read-only inspection of native Horde functions on Boltgun 2 CL 178136.
// Run via analyzeHeadless -import ... -readOnly -noanalysis -postScript HordeCheck.java
// @category Boltgun
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;

public class HordeCheck extends GhidraScript {
    public void run() throws Exception {
        if (!currentProgram.getName().equals("Boltgun2-Win64-Shipping.exe")) throw new Exception("Wrong program");
        DecompInterface decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        try {
            check(decomp, 0x140fef690L, "IsHordeModeImpl");
            check(decomp, 0x144b87c60L, "IsHordeMode");
            check(decomp, 0x144bd7430L, "StartHordeMode");
            check(decomp, 0x144be05a0L, "EndHordeMode");
            check(decomp, 0x144be5820L, "GetIsHordeCompleted");
            check(decomp, 0x144be5800L, "GetHordeStatsForDifficulty");
        } finally { decomp.dispose(); }
    }
    private void check(DecompInterface decomp, long addr, String name) throws Exception {
        disassemble(toAddr(addr));
        Function f = getFunctionAt(toAddr(addr));
        if (f == null) f = createFunction(toAddr(addr), name);
        if (f == null) throw new Exception("No function at " + Long.toHexString(addr));
        var result = decomp.decompileFunction(f, 30, monitor);
        if (result.decompileCompleted()) println(name + " " + f.getEntryPoint() + "\n" + result.getDecompiledFunction().getC());
        else println(result.getErrorMessage());
    }
}
