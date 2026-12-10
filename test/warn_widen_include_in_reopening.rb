# An include in a reopening of a class makes a hidden method behind the
# module's copy (`def <hidden>(byte) = super`, run until the include has
# run), placed at the module's def. The program did not write it, so
# --warn-widen does not name its parameter and --emit-types gives the
# parameter `byte` one record, the module method's (the Makefile's
# infer-test compiles this with --warn-widen and --emit-types).
module Reader
  def expect(byte)
    @index += 1 if @text.getbyte(@index) == byte
    @index
  end
end

class Lexer
end

class Lexer
  include Reader
  def initialize(text)
    @text = text
    @index = 0
  end
end

p Lexer.new("A").expect(65)
