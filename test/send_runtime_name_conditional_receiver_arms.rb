# A send of a name the run gives, on a receiver that is a conditional (a bare
# call method_missing may answer, in a block instance_exec runs): each arm
# keeps the receiver, a mutator's arm too.
class Example
  def initialize(lets) = (@lets = lets; @memo = {})
  def method_missing(name, *args)
    return @memo[name] ||= @lets[name].call if @lets.key?(name)
    super
  end
end
BODIES = []
def it(&body) = BODIES << body
it { list.__send__([:equal?, :itself][ARGV.size], list) }
it { list.__send__([:first, :last][ARGV.size]) }
ex = Example.new({ list: proc { [1, 2, 3] } })
BODIES.each { |body| p ex.instance_exec(&body) }
