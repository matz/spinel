# IO.popen with a mode that names an encoding to convert to ("w:UTF-16LE")
# is not implemented: a compile-time refusal, not a NoMethodError the first
# time the line runs.
def write_to_child
  IO.popen(["sh", "-c", "cat; exit 4"], "w:UTF-16LE") { |io| io.write("through popen\n") }
  p $?.to_i >> 8
end

write_to_child
