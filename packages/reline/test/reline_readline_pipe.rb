# Reline.readline on a pipe: the input is not a terminal, so each line is read
# as it comes and the history takes it. The rendering goes to Reline.output,
# pointed at the null device here, so only the answers reach stdout.
ENV["TERM"] = "dumb"
ENV["INPUTRC"] = File::NULL
require "reline"
Reline.output = File.open(File::NULL, "w")
line = Reline.readline("> ", true)
p line, Reline::HISTORY.to_a
p Reline.readline("again> ", false)
p Reline.readline("end> ")
