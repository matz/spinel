require_relative "endproc"
EndProc.later("first")
EndProc.later("second")
GC.start
