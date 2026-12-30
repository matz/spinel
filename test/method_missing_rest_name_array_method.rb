# As test/method_missing_rest_name.rb, where the program gives Array a method of a name the method_missing reads its rest
# by: that one may change the name.
class Array
  def empty?
    self[0] = :hidden if self[0] == :shown
    false
  end
end

class Target
  def shown(*a) = [:shown, a]
  def hidden(*a) = [:hidden, a]
end

class Proxy
  def initialize(to) = @to = to
  def respond_to_missing?(*) = true

  def method_missing(*args)
    return if args.empty?
    @to.send(*args)
  end
end

p Proxy.new([Target.new, 3, nil][ARGV.join.to_i]).shown(1)
