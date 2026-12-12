# io.send(:gets) / send(:readline): StringIO's own methods, not Kernel's
# private functions of the names (the send answered nil, its value dropped).
require 'stringio'
io = StringIO.new("this>is>an")
p io.send(:gets, ">")
p io.send(:readline, ">")
p io.send(:gets)
p io.send(:gets)
@io = StringIO.new("a\nb\n")
p @io.send(:gets)
p @io.send(:readline, chomp: true)
p io.public_send(:gets)
