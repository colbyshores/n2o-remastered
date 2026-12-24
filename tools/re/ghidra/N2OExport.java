// N2OExport.java v1.00 -- names, types and prototypes in; pseudo-C out, one file per function.
// Arguments: functions.tsv (address end name), n2o_types.h, prototypes.txt, output folder,
// gp value, parameters.txt.
// Run by tools/re/n2o_ghidra.py; the output is a hypothesis, not evidence.
//@category N2O
import java.io.*;
import java.math.BigInteger;
import java.nio.file.*;
import java.util.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.app.util.cparser.C.CParser;
import ghidra.app.util.parser.FunctionSignatureParser;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.HighFunctionDBUtil;
import ghidra.program.model.symbol.SourceType;

public class N2OExport extends GhidraScript {
    public void run() throws Exception {
        String[] a = getScriptArgs();
        Path out = Paths.get(a[3]);
        Files.createDirectories(out);
        FunctionManager fm = currentProgram.getFunctionManager();
        List<Function> functions = new ArrayList<>();
        Register gp = currentProgram.getRegister("gp");
        Address low = currentProgram.getMinAddress(), high = currentProgram.getMaxAddress();
        currentProgram.getProgramContext().setValue(gp, low, high, new BigInteger(a[4], 16));

        for (String line : Files.readAllLines(Paths.get(a[0]))) {
            String[] f = line.split("\t");
            Address start = toAddr(f[0]), last = toAddr(f[1]).subtract(1);
            AddressSet body = new AddressSet(start, last);
            Function fn = fm.getFunctionAt(start);
            if (fn == null) {
                for (Iterator<Function> it = fm.getFunctionsOverlapping(body); it.hasNext();)
                    fm.removeFunction(it.next().getEntryPoint());
                new DisassembleCommand(start, body, true).applyTo(currentProgram, monitor);
                fn = fm.createFunction(f[2], start, body, SourceType.USER_DEFINED);
            } else {
                fn.setName(f[2], SourceType.USER_DEFINED);
            }
            functions.add(fn);
        }

        DataTypeManager dtm = currentProgram.getDataTypeManager();
        if (Files.exists(Paths.get(a[1])))
            new CParser(dtm, true, null).parse(new FileInputStream(a[1]));
        if (Files.exists(Paths.get(a[2]))) {
            FunctionSignatureParser parser = new FunctionSignatureParser(dtm, null);
            for (String line : Files.readAllLines(Paths.get(a[2]))) {
                if (line.isBlank() || line.startsWith("#"))
                    continue;
                String[] f = line.trim().split("\\s+", 2);
                Function fn = fm.getFunctionAt(toAddr(f[0]));
                try {
                    FunctionSignature sig = parser.parse(null, f[1].replaceFirst("\\bF\\(", fn.getName() + "("));
                    new ApplyFunctionSignatureCmd(fn.getEntryPoint(), sig, SourceType.USER_DEFINED).applyTo(currentProgram);
                } catch (Exception e) {
                    println("prototype " + line + ": " + e.getMessage());
                }
            }
        }

        // parameters.txt: "ADDRESS G" / "ADDRESS OG": the leading parameters are Game*, Object*, Player*.
        Map<Address, String> leading = new LinkedHashMap<>();
        if (Files.exists(Paths.get(a[5])))
            for (String line : Files.readAllLines(Paths.get(a[5])))
                if (!line.isBlank() && !line.startsWith("#"))
                    leading.put(toAddr(line.split("\\s+")[0]), line.split("\\s+")[1]);

        DecompInterface decomp = new DecompInterface();
        DecompileOptions options = new DecompileOptions();
        options.setMaxPayloadMBytes(200);
        decomp.setOptions(options);
        decomp.openProgram(currentProgram);
        for (Map.Entry<Address, String> e : leading.entrySet()) {
            Function fn = fm.getFunctionAt(e.getKey());
            if (fn == null)
                continue;
            DecompileResults r = decomp.decompileFunction(fn, 240, monitor);
            if (r.getHighFunction() == null)
                continue;
            HighFunctionDBUtil.commitParamsToDatabase(r.getHighFunction(), true,
                HighFunctionDBUtil.ReturnCommitOption.NO_COMMIT, SourceType.USER_DEFINED);
            for (int i = 0; i < e.getValue().length() && i < fn.getParameterCount(); i++) {
                String type = switch (e.getValue().charAt(i)) {
                    case 'G' -> "Game"; case 'O' -> "Object"; case 'P' -> "Player"; default -> null; };
                if (type == null)
                    continue;
                DataType dt = dtm.getDataType("/" + type);
                if (dt == null)
                    for (Iterator<DataType> it = dtm.getAllDataTypes(); dt == null && it.hasNext();) {
                        DataType d = it.next();
                        if (d instanceof Structure && d.getName().equals(type))
                            dt = d;
                    }
                fn.getParameter(i).setDataType(new PointerDataType(dt), SourceType.USER_DEFINED);
                fn.getParameter(i).setName(type.equals("Game") ? "g" : type.equals("Object") ? "o" : "p",
                                           SourceType.USER_DEFINED);
            }
        }
        decomp.flushCache();
        int done = 0;
        for (Function fn : functions) {
            if (monitor.isCancelled())
                break;
            DecompileResults r = decomp.decompileFunction(fn, 240, monitor);
            String text = r.getDecompiledFunction() == null ? "/* failed: " + r.getErrorMessage() + " */\n"
                                                            : r.getDecompiledFunction().getC();
            Files.writeString(out.resolve(String.format("%08X.c", fn.getEntryPoint().getOffset())),
                              "/* " + fn.getName() + ": decompiler output, a hypothesis. */\n" + text);
            done++;
        }
        println("N2OExport: " + done + " functions written to " + out);
    }
}
