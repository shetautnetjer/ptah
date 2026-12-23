// Collect a single function from a controlled owned fixture.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
public class PtahDecompile extends GhidraScript {
  public void run() throws Exception {
    Function f=getGlobalFunctions("f3").get(0);
    DecompInterface d=new DecompInterface();
    try {
      if(!d.openProgram(currentProgram)) throw new Exception("open failed");
      var r=d.decompileFunction(f,20,monitor);
      if(!r.decompileCompleted()) throw new Exception(r.getErrorMessage());
      println("PTAH_GHIDRA_START");
      println(r.getDecompiledFunction().getC());
      println("PTAH_GHIDRA_END");
    } finally { d.dispose(); }
  }
}
