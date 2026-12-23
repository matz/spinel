# A send by a run-time name in a module's instance method, run on a module
# that extends the module: self is the extender.
module Base
  %w(locale backend).each do |name|
    module_eval <<-RUBY, __FILE__, __LINE__ + 1
      def #{name} = :#{name}
    RUBY
  end

  def handle(handling, a, b, c, options)
    case handling
    when :raise then raise a
    else
      case handler = options[:handler] || locale
      when :locale then send(handling, a, b, c, options)
      else send(handler, a, b, c, options)
      end
    end
  end

  def go(name, *args) = send(name, *args)
  def raise_it(a, b, c, o) = [:raised, a, b, c, o]
  def pair(x, y) = [locale, x, y]
end

module First
  extend Base
  def self.own(x) = [:first, x]
end

module Second
  extend Base
  def self.pair(x, y) = [:second, x, y]
  def self.own(x) = [:second_own, x]
end

class Includer
  include Base
  def own(x) = [:includer, x]
end

module Itself
  extend self

  def go(name, *args) = send(name, *args)
  def twice(x) = x * 2
end

p First.handle(:raise_it, 1, 2, 3, {}), Second.handle(:raise_it, 4, 5, 6, {})
p First.handle(:raise_it, 1, 2, 3, { handler: :raise_it })
[First, Second].each { |m| p m.go(:pair, 1, 2), m.go(:own, 3) }
p Includer.new.go(:pair, 6, 7), Includer.new.go(:own, 8)
p Itself.go(:twice, 9)

# through an alias of the module, and beside a body that calls a method of
# its own extension, or a class extending another module of the same name
Alias = Base
module Aliased
  extend Alias
end
module NoiseBase
  def noise = 1
end
module Noise
  extend NoiseBase
  def self.go(a) = a
  go 1
end
module Other
  module Base
  end
end
class Unrelated
  extend Other::Base
end
p Aliased.go(:pair, 10, 11)
