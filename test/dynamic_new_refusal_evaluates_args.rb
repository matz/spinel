# spinel: not-cruby -- CRuby builds the Struct; Spinel refuses a block its yielding initialize can take only as a literal, after the arguments ran
# A splat `klass.new(*make_args, &blk)` on a class value the run gives,
# where the class's initialize yields and has no proc form: the arm that
# refuses the block runs the call's arguments first, as CRuby evaluates
# them before the call, each in its own order (a keyword value's after the
# splat before it). The keyword form evaluates them inside the arm taken,
# and the refusal arm raised before make_args ran.
Point = Struct.new(:x) do
  def initialize(x, y: 0)
    super(x)
    yield self if block_given?
  end
end
class Plain
  attr_reader :x
  def initialize(x) = @x = x
end
$made = 0
def make_args = ($made += 1; puts "args made"; [7])
def make_kw = (puts "kw made"; 1)
kinds = { point: Point, plain: Plain }
pick = ->(k) { kinds[k] }
blk = proc { |o| o }
begin
  pick.(:point).new(*make_args, &blk)
rescue NotImplementedError => e
  puts "refused"
end
begin
  pick.(:point).new(*make_args, y: make_kw, &blk)
rescue NotImplementedError => e
  puts "refused"
end
p $made
p [Point, Plain].map(&:name)
