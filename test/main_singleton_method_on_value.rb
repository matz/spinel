# main's singleton method (def self.m at the top level) called on a value
# that holds main: o = self, a parameter, an Array element.
def self.foo = 1
o = self
p o.foo
o = self
p((o.greet rescue $!.class))
def self.greet = "hi"
p o.greet
def call_it(x) = x.greet
p call_it(self)
p((call_it(Object.new) rescue $!.class))
a = [self, 1]
p a.map { |v| (v.greet rescue $!.class) }
def self.hidden = 2
class << self
  private :hidden
end
p((o.hidden rescue $!.class))
