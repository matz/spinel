# A file of the program that is not in the native part: the interpreter
# of the binary runs it, and the file is in the binary.
module Label
  def self.of(total) = eval("\"#{total} words\"")
end
