# --ext-class all on a program whose call splices builtins/process_detach.rb:
# its Process module is the compiler's, and the table exports none of it.
# Exported, Process.detach starts a Thread, and the library went on the
# threaded runtime for a program that starts none.
p Process.kill(0, Process.pid)
