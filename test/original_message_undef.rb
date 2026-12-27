# a program that undefines the name is left without the builtin definition
class Bare < LoadError
  undef original_message
end
e = Bare.new("x")
p((e.original_message rescue $!.class))
p e.respond_to?(:original_message)
