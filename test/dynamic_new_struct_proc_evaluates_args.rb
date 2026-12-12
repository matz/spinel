# A splat `klass.new(*make_args, &blk)` on a class value the run gives,
# where the class's initialize yields and has no proc form (a Struct's):
# the call's arguments run once, in their own order (a keyword value's
# after the splat before it), and the body yields to the proc. Blockless,
# the same with keywords: the splat's gather reads the arguments that ran
# first.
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
blk = proc { |o| o.x += 1 }
p pick.(:point).new(*make_args, &blk)
p pick.(:point).new(*make_args, y: make_kw, &blk)
p pick.(:point).new(*make_args, y: make_kw)
p pick.(:plain).new(*make_args).x
p $made
p [Point, Plain].map(&:name)
# The block expression of a class-value new runs once, beside a Struct
# new with a proc of its own in the arguments.
$runs = 0
def get_block(tag) = ($runs += 1; puts "get_block #{tag} #{$runs}"; proc { |o| o.x = [o.x, tag] })
p pick.(:point).new(1, &get_block(:a))
p pick.(:point).new(Point.new(2, &get_block(:inner)), &get_block(:outer))
p $runs
