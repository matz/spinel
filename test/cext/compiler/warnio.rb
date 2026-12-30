require_relative "warnio"
require "stringio"

def caught(text)
  $stderr = StringIO.new
  p WarnIO.emit(text)
  message = $stderr.string
  $stderr = STDERR
  p message.gsub(/^\S+:\d+: /, "")
end

caught("grün")
$VERBOSE = nil
caught("quiet")
$VERBOSE = false
caught("again")
caught("end
")

reader, writer = IO.pipe
$stderr = writer
WarnIO.emit("pipe")
$stderr = STDERR
writer.close
p reader.read.gsub(/^\S+:\d+: /, "")
reader.close
