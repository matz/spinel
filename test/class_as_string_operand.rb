# A class or a module where a String is taken: TypeError when it is read, as
# for any other value with no #to_str.
class Scope
  def initialize(user, scope)
    @user = user
    @scope = scope
  end
  def name = "#{@user} #{@scope.name}"
end

# A #to_str of another class's instances is not the class's.
class Label
  def to_str = "label"
end

def try
  p yield
rescue TypeError => e
  puts e.message
end

# The class is known at run time only, and may be File, whose second argument
# is the mode.
def scoped(klass, scope) = klass.new("bob", scope)
p scoped([Scope, 3][0], Scope).name
try { scoped([File, 3][0], Scope) }

try { File.new(__FILE__, String) }
try { File.exist?(String) }
try { "a" + String }
try { "a" + Label }
try { "a" + Label.new }
try { "abc".include?(String) }
try { "abc".start_with?(Comparable) }
try { File.join("a", String) }
try { "abc".index(String) }
try { ["a", "b"].join(String) }
try { ENV[String] }
