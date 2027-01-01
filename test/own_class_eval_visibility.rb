# A class's own class_eval beside a visibility word: the call runs it, or is refused where the word names it.
def try
  yield
rescue NoMethodError => e
  e.message
end
class K1
  def self.class_eval(*a) = :own
  private
  def x = 1
end
p(try { K1.class_eval { 6 } })
def try
  yield
rescue NoMethodError => e
  e.message
end
class K2
  class << self
    def class_eval(*a) = :own
    private
    def x = 1
  end
end
p(try { K2.class_eval { 6 } })
def try
  yield
rescue NoMethodError => e
  e.message
end
class K3
  class << self
    private
    def class_eval(*a) = :own
    public
    def x = class_eval { 5 }
  end
end
p(try { K3.class_eval { 6 } })
p K3.x
def try
  yield
rescue NoMethodError => e
  e.message
end
class K4
  def self.class_eval(*a) = :own
  def self.y = class_eval { 3 }
  def self.z = 1
  private_class_method :z
end
p(try { K4.class_eval { 6 } })
p K4.y
def try
  yield
rescue NoMethodError => e
  e.message
end
class K5
  private_class_method def self.class_eval(*a) = :own
  def self.y = class_eval { 3 }
  def self.w = self.class_eval { 3 }
end
p(try { K5.class_eval { 6 } })
p K5.y, K5.w
class L5 < K5; end
p(try { L5.class_eval { 6 } })
class M5 < K5
  public_class_method :class_eval
end
p(try { M5.class_eval { 6 } })
def try
  yield
rescue NoMethodError => e
  e.message
end
class K6
  class << self
    def class_eval(*a) = :own
    private :class_eval
    protected def instance_eval(*a) = :own2
  end
end
p(try { K6.class_eval { @iv = 6 } })
p(try { K6.instance_eval { @iv = 6 } })
x = K6.class_eval { 1 } rescue 9
p x
K6.class_eval { puts "no" } rescue puts "raised"
begin
  K6.class_eval { 1 }
rescue NoMethodError => e
  p e.name, e.receiver, e.args
end
def early = K6.class_eval { 1 }
p((early rescue $!.message))
class Late6
  def self.class_eval(*a) = :late
end
p Late6.class_eval { 6 }
class Late6
  private_class_method :class_eval
end
p((Late6.class_eval { 6 } rescue $!.message))
Late6.public_class_method :class_eval
p((Late6.class_eval { 6 } rescue $!.message))
module Ext6
  def class_eval(*a) = :ext
  private :class_eval
  def go = class_eval { 1 }
end
class E16; extend Ext6; end
p((E16.class_eval { 6 } rescue $!.message), E16.go)
module Ext26
  def class_eval(*a) = :ext2
end
class E26; extend Ext26; private_class_method :class_eval; end
p((E26.class_eval { 6 } rescue $!.message))
