class A
  X = 1
  def self.const_defined?(n, inh = true) = :cd
end
class D
  W = 1
end
[A, D].each { |c| p c.const_defined?(:X) }
