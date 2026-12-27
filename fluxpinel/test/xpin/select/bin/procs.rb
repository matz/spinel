# A program whose compiled methods answer a Proc to a file that the
# interpreter runs (plugins/procs.rb): a Proc of a compiled block, a
# lambda, the block that the file passed, a Proc inside a Hash, a Proc
# for a trap and a Proc that reads an instance variable of its self.
class Maker
  def self.mk = proc { |x| x + 1 }
  def self.lam = lambda { |a, b| a * b }
  def self.same(&block) = block
  def self.table = { inc: mk, all: [lam] }
  def self.trp = proc { |_| puts "trapped" }

  def initialize = @x = :maker
  def ivy = proc { @x }
end

# An instance_exec of the compiled part: spinel then compiles a Proc so
# that it takes another self, and Host#ivy is such a Proc.
class Host
  def initialize = @x = :host
  def ivy = proc { @x }
  def self.on_other(&b) = Other.new.instance_exec(&b)
end

class Other < Host
  def initialize = @x = :other
end

p Other.new.instance_exec(&Host.new.ivy), Host.on_other { 3 }

load File.join(__dir__, "../plugins", "#{ARGV[0]}.rb")
