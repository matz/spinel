# spinel: not-cruby -- CRuby builds the Struct; Spinel refuses a block its yielding initialize can take only as a literal, after the arguments ran
# A splat `klass.new(*make_args, &blk)` on a class value the run gives,
# where the class's initialize yields and has no proc form: the arm that
# refuses the block runs the call's arguments first, as CRuby evaluates
# them before the call. The keyword form evaluates them inside the arm
# taken, and the refusal arm raised before make_args ran.
Point = Struct.new(:x) do
  def initialize(x)
    super
    yield self if block_given?
  end
end
class Plain
  attr_reader :x
  def initialize(x) = @x = x
end
$made = 0
def make_args = ($made += 1; puts "args made"; [7])
kinds = { point: Point, plain: Plain }
pick = ->(k) { kinds[k] }
blk = proc { |o| o }
begin
  pick.(:point).new(*make_args, &blk)
rescue NotImplementedError => e
  puts "refused"
end
p $made
p [Point, Plain].map(&:name)
