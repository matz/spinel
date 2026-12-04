# send and public_send with a name computed at run time, ending in `?`, call
# the receiver's method_missing when no method of the name exists
# (ActiveSupport's StringInquirer: `env.public_send(predicate)`), and the
# method of the name where one exists.
class Inq
  def method_missing(name, *args) = "mm #{name} #{args.inspect}"
  def respond_to_missing?(name, include_private = false) = name.end_with?("?")
  def own? = :own
  private def hid? = :hid
end
class Inquirer < String
  def method_missing(name, *args)
    name.end_with?("?") ? self == name[0..-2] : super
  end
  def respond_to_missing?(name, include_private = false) = name.end_with?("?") || super
end
def check(name) = Inq.new.public_send(name)
def pred(obj, name) = obj.public_send(name)
def sendit(obj, name, *args) = obj.send(name, *args)
p check(:a?), check(:b!), check(:c), check(:own?), check(:hid?)
p sendit(Inq.new, :hid?), sendit(Inq.new, :nil?), sendit(Inq.new, :q?, 1, 2)
%i[x! y? z].each { |n| p Inq.new.public_send(n) }
n = "w?"
p Inq.new.public_send(n), Inq.new.public_send(n.to_sym)
env = Inquirer.new("production")
p pred(env, :production?), pred(env, :development?), pred(env, :empty?), pred(env, :frozen?)
p sendit(env, :start_with?, "prod"), sendit(env, :end_with?, "x")
