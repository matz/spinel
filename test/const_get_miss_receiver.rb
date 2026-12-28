# The NameError of const_get and const_defined? with a name known only at run
# time has the class or module of the lookup as its receiver.
class K
  A = 1
  def go(n) = self.class.const_get(n)
  def self.go(n) = const_get(n)
end
class Sub < K; end
module Outer
  class In; end
  module Deep; end
end

def try
  p yield
rescue NameError => e
  p [e.class, e.message, e.name.to_s, e.receiver]
end

no = ["NO_SUCH"].first
sym = [:NO_SUCH].first
try { K.const_get(no) }
try { K.const_get(sym) }
try { K.const_get(no, false) }
try { Sub.const_get(no) }
try { Outer.const_get(no) }
try { Outer::In.const_get(no) }
try { Object.const_get(no) }
try { String.const_get(no) }
try { Comparable.const_get(sym) }
try { Math.const_get(no) }
try { Kernel.const_get(no) }
try { K.new.go(no) }
try { Sub.new.go(no) }
try { K.go(sym) }
try { Sub.go(sym) }
[K, Outer, Float].each { |k| try { k.const_get(no) } }

# a path stops in the class whose constant is missing
try { Object.const_get(["Outer::NO_SUCH"].first) }
try { Object.const_get(["Outer::In::NO_SUCH"].first) }
try { Outer.const_get(["In::NO_SUCH"].first) }
try { Outer.const_get(["Deep::NO_SUCH"].first) }
try { Object.const_get(["Math::NO_SUCH"].first) }

# a name no constant can have
["lower", "A b", "A-b", "", "In::lower"].each do |n|
  try { Outer.const_get(n) }
  try { Outer.const_defined?(n) }
end
try { Object.const_get(["lower"].first) }
try { Object.const_defined?(["lower"].first) }
try { String.const_defined?(["lower"].first) }
try { K.const_defined?([:lower].first) }

# what is there still answers
try { K.const_get(["A"].first) }
try { Object.const_get(["Outer::In"].first) }
try { K.const_defined?(["A"].first) }
try { K.const_defined?(no) }
try { Outer.const_defined?(["In::NO_SUCH"].first) }
