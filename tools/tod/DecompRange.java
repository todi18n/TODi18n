import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DecompRange extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        long lo = Long.parseLong(a[0], 16), hi = Long.parseLong(a[1], 16);
        String out = a[2];
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        PrintWriter pw = new PrintWriter(new FileWriter(out));
        AddressSet set = new AddressSet(toAddr(lo), toAddr(hi));
        FunctionManager fm = currentProgram.getFunctionManager();
        java.util.HashSet<Long> keep = new java.util.HashSet<>();
        for (int i = 3; i < a.length; i++) keep.add(Long.parseLong(a[i], 16));
        FunctionManager fm0 = currentProgram.getFunctionManager();
        java.util.ArrayList<Function> del = new java.util.ArrayList<>();
        for (Function f : fm0.getFunctions(new AddressSet(toAddr(lo), toAddr(hi)), true))
            if (!keep.contains(f.getEntryPoint().getOffset())) del.add(f);
        for (Function f : del) fm0.removeFunction(f.getEntryPoint());
        for (int i = 3; i < a.length; i++) {
            Address ad = toAddr(Long.parseLong(a[i], 16));
            if (fm.getFunctionAt(ad) == null) { disassemble(ad); createFunction(ad, null); }
        }
        FunctionIterator it = fm.getFunctions(set, true);
        int n = 0;
        while (it.hasNext()) {
            Function f = it.next();
            DecompileResults r = di.decompileFunction(f, 60, monitor);
            pw.println("// ==== " + f.getName() + " @ " + f.getEntryPoint());
            if (r.decompileCompleted()) pw.println(r.getDecompiledFunction().getC());
            else pw.println("// failed: " + r.getErrorMessage());
            n++;
        }
        pw.close();
        println("decompiled " + n);
    }
}
