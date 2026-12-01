# Top-level method definitions whose names collide with capitalized C
# identifiers in the runtime (sp_String, sp_Rational, sp_Complex, sp_Time,
# sp_Range, sp_File, sp_Exception, sp_Proc, sp_Regexp, sp_Object, ...) must
# mangle with the rb_ infix instead of redefining runtime typedefs/symbols.

def String(x) = "custom_str:#{x}"
def Rational(a, b = 1) = "custom_rat:#{a}/#{b}"
def Complex(a, b = 0) = "custom_cmp:#{a}+#{b}i"
def Time(x) = "custom_time:#{x}"
def Range(a, b) = "custom_range:#{a}..#{b}"
def File(x) = "custom_file:#{x}"
def Exception(x) = "custom_exc:#{x}"
def Proc(x) = "custom_proc:#{x}"
def Regexp(x) = "custom_re:#{x}"
def Object(x) = "custom_obj:#{x}"
def String_extra(x) = "custom_str_extra:#{x}"

class Caller
  def run_all
    [
      String(42),
      self.String(99),
      Rational(3, 4),
      self.Rational(5),
      Complex(1, 2),
      self.Complex(7),
      Time("now"),
      Range(1, 5),
      File("a.rb"),
      Exception("boom"),
      Proc("p"),
      Regexp("re"),
      Object("o"),
      String_extra("ok")
    ]
  end
end

p String(1)
p self.String(2)
p Rational(1, 3)
p self.Rational(2, 5)
p Complex(3, 4)
p self.Complex(5, 6)
p Time("t")
p Range(2, 8)
p File("f")
p Exception("e")
p Proc("p")
p Regexp("r")
p Object("o")
p String_extra("x")
p Kernel.String(123)
p Kernel.Rational(1, 2)
p Kernel.Complex(2, 3)
p Caller.new.run_all
p send(:String, 7)
p send(:Rational, 8, 9)
p send(:Complex, 10, 11)
