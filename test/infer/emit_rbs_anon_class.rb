# --emit-rbs declares a Class.new class under the constant that names it,
# and no class for one no constant names: its instance is untyped.
def mk = Class.new { def x = 1 }.new
p mk.x
Object.const_set(:Dyn, Class.new { def y = 2 })
def dyn = Dyn.new
p dyn.y

Record = Struct.new(:a) do
  puts :record
  def x = 3
end
p Record.new(0).x
