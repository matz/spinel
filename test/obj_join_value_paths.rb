# An answer of two subclasses of one class, typed that class, through the
# value of a rescue, a begin with an ensure, a loop's break, a catch, a
# lambda, a multiple assignment, a Struct's or a Data's member, a yield, a
# rescue modifier, a case/in, an if whose arms are several statements and
# an if/elsif with no else: each object keeps its own class and methods.

# a method body's rescue
class RModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class RBcf < RModel
  def name = "bcf #{@w}"
end
class RTl < RModel
  def name = "tl #{@w}"
end
def from_rescue(i)
  raise "x" if i.odd?
  RBcf.new(1)
rescue
  RTl.new(2)
end
p [from_rescue(0).name, from_rescue(1).name, from_rescue(1).class]

# a begin's value, a rescue arm of each class
class AModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class ABcf < AModel
  def name = "bcf #{@w}"
end
class ATl < AModel
  def name = "tl #{@w}"
end
def from_arms(i)
  begin
    raise ArgumentError if i.even?
    raise TypeError
  rescue ArgumentError
    ABcf.new(3)
  rescue TypeError
    ATl.new(4)
  end
end
p [from_arms(0).name, from_arms(1).name, from_arms(0).class]

# a begin with an ensure
class EModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class EBcf < EModel
  def name = "bcf #{@w}"
end
class ETl < EModel
  def name = "tl #{@w}"
end
def from_ensure(i)
  x = begin
    i.even? ? EBcf.new(5) : ETl.new(6)
  ensure
    nil
  end
  x
end
p [from_ensure(0).name, from_ensure(1).name]

# a loop's break
class LModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class LBcf < LModel
  def name = "bcf #{@w}"
end
class LTl < LModel
  def name = "tl #{@w}"
end
def from_loop(i)
  loop do
    break LBcf.new(7) if i.even?
    break LTl.new(8)
  end
end
p [from_loop(0).name, from_loop(1).name, from_loop(1).class]

# a catch: a thrown value and the block's own
class CModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class CBcf < CModel
  def name = "bcf #{@w}"
end
class CTl < CModel
  def name = "tl #{@w}"
end
def from_catch(i)
  catch(:done) do
    throw :done, CBcf.new(9) if i.even?
    CTl.new(10)
  end
end
p [from_catch(0).name, from_catch(1).name]

# a lambda's call
class PModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class PBcf < PModel
  def name = "bcf #{@w}"
end
class PTl < PModel
  def name = "tl #{@w}"
end
def from_lambda(i) = ->(k) { k.even? ? PBcf.new(11) : PTl.new(12) }.call(i)
puts from_lambda(0).name, from_lambda(1).name

# a multiple assignment, a swap among them
class MModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class MBcf < MModel
  def name = "bcf #{@w}"
end
class MTl < MModel
  def name = "tl #{@w}"
end
ma = MBcf.new(13)
mb = MTl.new(14)
ma, mb = mb, ma
mc = MBcf.new(15)
mc, md = MTl.new(16), 17
puts ma.name, mb.name, mc.name, md

# a Struct's member, positional and keyword_init, and a Data's, with `with`
class SModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class SBcf < SModel
  def name = "bcf #{@w}"
end
class STl < SModel
  def name = "tl #{@w}"
end
SBox = Struct.new(:o)
SKw = Struct.new(:o, keyword_init: true)
SDat = Data.define(:o)
sd = SDat.new(o: SBcf.new(20))
puts SBox.new(SBcf.new(18)).o.name, SBox.new(STl.new(19)).o.name,
     SKw.new(o: SBcf.new(21)).o.name, SKw.new(o: STl.new(22)).o.name,
     sd.o.name, sd.with(o: STl.new(23)).o.name, SDat.new(STl.new(24)).o.name

# a yield into a block parameter
class YModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class YBcf < YModel
  def name = "bcf #{@w}"
end
class YTl < YModel
  def name = "tl #{@w}"
end
def each_model
  yield YBcf.new(25)
  yield YTl.new(26)
end
each_model { |o| puts o.name }

# a rescue modifier, a subclass from either side, a raising call among them
class QModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class QBcf < QModel
  def name = "bcf #{@w}"
end
class QTl < QModel
  def name = "tl #{@w}"
end
def q_bad(i) = (raise "x" if i.even?; QBcf.new(27))
2.times { |i| q = (q_bad(i) rescue QTl.new(28)); puts q.name }

# a case/in's value
class KModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class KBcf < KModel
  def name = "bcf #{@w}"
end
class KTl < KModel
  def name = "tl #{@w}"
end
def from_case_in(i)
  k = case i
      in 0 then KTl.new(29)
      in Integer then KBcf.new(30)
      end
  k.name
end
2.times { |i| puts from_case_in(i) }

# the kept left of `||` and `&&`, beside a right side with setup of its own
class OModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class OBcf < OModel
  def name = "bcf #{@w}"
end
class OTl < OModel
  def name = "tl #{@w}"
end
def o_get(i) = i.zero? ? nil : OBcf.new(i)
def o_both(i) = i.zero? ? OTl.new(i) : OBcf.new(i)
2.times do |i|
  y = o_get(i) || OTl.new([i, 31].map { |v| v * 2 }.sum)
  z = o_get(i) || OTl.new(i + 33)
  a = o_both(i) && OTl.new([i, 35].sum)
  puts y.name, z.name, a.name
end

# an if/else whose arms are several statements
class IModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class IBcf < IModel
  def name = "bcf #{@w}"
end
class ITl < IModel
  def name = "tl #{@w}"
end
def from_if(i)
  m = if i.even?
    puts "even"
    IBcf.new(37)
  else
    puts "odd"
    ITl.new(38)
  end
  m.name
end
2.times { |i| puts from_if(i) }

# an if/elsif with no else: two subclasses and nil
class NModel
  def initialize(w) = @w = w
  def name = "model #{@w}"
end
class NBcf < NModel
  def name = "bcf #{@w}"
end
class NTl < NModel
  def name = "tl #{@w}"
end
def from_elsif(i)
  m = if i == 0 then NBcf.new(39) elsif i == 1 then NTl.new(40) end
  m ? m.name : "none"
end
3.times { |i| puts from_elsif(i) }
