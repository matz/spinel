module M
  @@m = "mod"
end
module N
  include M
  @@n = 2
  def self.has?(s) = class_variable_defined?("@@#{s}")
  def self.read(s) = class_variable_get(:"@@#{s}")
end
class A
  @@x = 1
  def self.has?(s) = class_variable_defined?("@@#{s}")
  def self.bare(s) = self.class_variable_get("@@#{s}")
end
class B < A
  include M
  @@y = [3]
end
class C
  def self.has?(name) = class_variable_defined?(name)
  def self.later = (@@z = 4)
end

def try
  p yield
rescue NameError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

%w[x y m n q].each do |s|
  p [s, B.class_variable_defined?("@@#{s}"), N.has?(s)]
end
%w[x y m].each { |s| try { B.class_variable_get("@@#{s}") } }
%w[n m q].each { |s| try { N.read(s) } }
p A.class_variables, B.class_variables, M.class_variables, N.class_variables
def list(k) = k.class_variables
p list(A), list(B), list(N)

p C.has?(:@@z)
C.later
p C.has?(:@@z), C.has?("@@z"), C.class_variables
["z", "@z", "@@1", "@@", :x].each { |n| try { C.has?(n) } }
[1, nil].each { |n| try { C.has?(n) } }

module Lazy
  def self.init = (@@later = 1)
end
class D
  include Lazy
  @@now = 2
  def self.fill = (@@after = 3)
  def self.drop = remove_class_variable(:@@now)
end
p D.class_variables, Lazy.class_variables, D.class_variable_defined?("@@#{:later}")
Lazy.init
D.fill
p D.class_variables.sort, list(Lazy)
D.drop
p D.class_variables.sort
