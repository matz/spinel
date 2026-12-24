# a definition with a computed name may replace the predicate of a module M
# extends: the superclass stays chosen at run time (CRuby prints A)
module Detector
  def on? = RUBY_ENGINE == "jruby"
end
module M
  extend Detector
end
[:on?].each { |n| Detector.send(:define_method, n) { true } }
class A; end
class B; end
Impl = if M.on?
  A
else
  B
end
class K < Impl; end
p K.superclass
