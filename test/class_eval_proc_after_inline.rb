# A Proc given to class_eval after another was written into its class in place.
class CepGrowTarget; end
klass, marker = Class, 1
b = proc do
  def install = Object.const_set(:CepGrowK, 1)
end
CepGrowTarget.class_eval(&b)
other = proc {}
CepGrowTarget.class_eval(&other)
CepGrowM = Module.new do
  def hi = "hi"
end
CepGrowTarget.new.install
p CepGrowK, klass, marker
