# Object.const_get of a name the run gives, called before the class it
# names is opened (in a block, or a method), is NameError there, as CRuby
# has it, and finds the class once its header has run.
h = {}
%w[a b].each { |s| h[s] = (Object.const_get(s.capitalize) rescue nil) }
class A; end
p h
def find(n) = (Object.const_get(n) rescue :missing)
n = ["B"][0]
p find(n)
class B; end if ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
p find(n), Object.const_get(["A"][0])
p Object.const_defined?(n), Object.const_defined?(["C"][0])
