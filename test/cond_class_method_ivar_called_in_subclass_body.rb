# A class method defined under a condition, memoizing a class-level ivar,
# called bare in a subclass's body stores into that subclass's ivar, not
# a sibling subclass's.
class Base
  def self.reg = (@reg ||= []) if ARGV.empty?
end
class C < Base
  reg << 1
end
class D < Base; end
class E < Base
  reg << 5
end
p D.reg, C.reg, E.reg

class SBase
  def self.buf = (@buf ||= +"") if ARGV.empty?
end
class SC < SBase
  buf << "c"
end
class SD < SBase; end
p SD.buf, SC.buf

class HBase
  def self.tab = (@tab ||= {}) if ARGV.empty?
end
class HC < HBase
  tab[:c] = 1
end
class HD < HBase; end
p HD.tab, HC.tab

class BBase
  def self.lst; @lst = [] if @lst.nil?; @lst; end if ARGV.empty?
end
class BC < BBase
  lst << 2
end
class BD < BBase; end
p BD.lst, BC.lst

class Model
  if ARGV.empty?
    def self.registry = (@registry ||= [])
    def self.param(name) = registry << name
  end
end
class Req < Model
  param :path
end
class Other < Model; end
p Req.registry, Other.registry
