# private_method_defined?, protected_method_defined?, public_method_defined?
# and method_defined? on builtin classes and their subclasses, with the
# inherit argument, answer as CRuby does

class Sub < StandardError; end
class Plain; def pub; end; private def priv; end; end
module Mix; end
class Inc; include Comparable; end

[StandardError, Exception, Sub, Object, String, Integer, Array, Hash, Kernel, Comparable, Inc, Plain, Mix, Module, Class].each do |k|
  %i[foo puts initialize message to_s inspect raise format <=> clamp upcase succ each freeze method_missing respond_to_missing? object_id instance_variable_get].each do |m|
    r = [k.method_defined?(m), k.public_method_defined?(m), k.private_method_defined?(m), k.protected_method_defined?(m),
         k.method_defined?(m, false), k.public_method_defined?(m, false), k.private_method_defined?(m, false),
         k.protected_method_defined?(m, false)]
    puts "#{k} #{m} #{r.map { _1 ? 1 : 0 }.join}"
  end
end

p StandardError.private_method_defined?(:foo)
p StandardError.private_method_defined?(:puts)
p Plain.private_method_defined?(:priv), Plain.public_method_defined?(:pub), Plain.private_method_defined?(:pub)
p Sub.private_method_defined?(:initialize), Sub.private_method_defined?(:initialize, false)

p BasicObject.private_method_defined?(:puts), Class.new(BasicObject).private_method_defined?(:puts),
  BasicObject.private_method_defined?(:require, true)
p BasicObject.private_method_defined?(:initialize), Class.new(BasicObject).private_method_defined?(:method_missing)
p Class.new.private_method_defined?(:puts), Module.new.private_method_defined?(:puts)
[5, nil, 1.5].each do |v|
  begin
    String.private_method_defined?(v)
  rescue TypeError => e
    puts e.message
  end
end
p String.private_method_defined?("puts")

# BasicObject's public methods, and the modules that the program mixes into a builtin class
p Class.new(BasicObject).public_method_defined?(:__send__), Class.new(BasicObject).method_defined?(:__id__),
  Class.new(BasicObject).method_defined?(:inspect), Class.new(BasicObject).public_method_defined?(:__send__, false),
  Class.new(BasicObject).public_method_defined?(:instance_eval), BasicObject.public_method_defined?(:__send__, false)
class Mixed; end
p Mixed.private_method_defined?(:sqrt)
String.include(Math)
Mixed.include(Math)
p String.private_method_defined?(:sqrt), String.private_method_defined?(:sqrt, false), String.method_defined?(:sqrt)
p Mixed.private_method_defined?(:sqrt), Mixed.private_method_defined?(:sqrt, false)
p Array.method_defined?(:clamp)
Array.prepend(Comparable)
p Array.method_defined?(:clamp), Array.method_defined?(:clamp, false), Array.public_method_defined?(:clamp)
