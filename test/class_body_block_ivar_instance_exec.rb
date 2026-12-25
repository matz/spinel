# A block written in a class body and kept, then run by an instance_exec of
# an instance: its @ivars are the instance's, as its bare calls are. They
# read the class's own (nil here) and wrote there, without an error.
class Base
  BLOCKS = []
  def self.register(&block)
    BLOCKS << block
  end
  def initialize; @user = "ann"; end
  def run
    BLOCKS.each { |b| instance_exec(&b) }
  end
end
class Page < Base
  register { puts "read #{@user.inspect}" }
  register { @user = "bob" }
  register { @count ||= 1; @count += 1 }
  register { puts "again #{@user.inspect} #{@count}" }
  register { puts defined?(@user).inspect, defined?(@nope).inspect }
  register { [1, 2].each { |i| puts "in each #{@user} #{i}" } }
  register { [1, 2].each { |i| @count += i } ; p @count }
end
Page.new.run
p Page.instance_variable_get(:@user)

# one block, kept in the class's own ivar
class Single
  def self.before(&b)
    @before = b
  end
  def self.hook = @before
  before { puts "read #{@user.inspect}" }
  def initialize; @user = "ann"; end
  def run = instance_exec(&self.class.hook)
end
Single.new.run

# the same block called by the class: the class's ivars there
class Both
  HOOKS = []
  @user = "class user"
  def self.on(&b)
    HOOKS << b
  end
  on { "user #{@user.inspect}" }
  on { @user = @user.to_s + "!"; @user }
  def self.user = @user
  def initialize; @user = "ann"; end
  attr_reader :user
  def run = HOOKS.map { |h| instance_exec(&h) }
  def self.go = HOOKS.map { |h| h.call }
end
page = Both.new
p page.run
p Both.go
p page.user, Both.user

# a lambda and a proc literal
class Lits
  HOOKS = []
  HOOKS << lambda { |*| puts "l #{@user.inspect}" }
  HOOKS << proc { puts "p #{@user.inspect}" }
  HOOKS << -> (*) { puts "s #{@user.inspect}" }
  def initialize; @user = "ann"; end
  def run = HOOKS.each { |h| instance_exec(&h) }
end
Lits.new.run

# only called: the module's and the class's own, as before
module M
  @log = []
  H = proc { |x| @log << x; @log.size }
  def self.log = @log
end
M::H.call(1); p M::H.call(2); p M.log
class K
  L = []
  @n = 3
  def self.keep(&b) = L << b
  keep { @n }
  keep { @n += 1 }
  def self.go = L.map(&:call)
end
p K.go
p K.go

# kept in a Hash
class Table
  def self.keep(k, pr) = (@table ||= {})[k] = pr
  def self.table = @table
  def initialize; @user = "ann"; end
  keep :a, -> { "a #{@user}" }
  keep :b, proc { |x| "b #{@user} #{x}" }
  def go = self.class.table.map { |k, v| v.lambda? ? instance_exec(&v) : instance_exec(k, &v) }
end
p Table.new.go
