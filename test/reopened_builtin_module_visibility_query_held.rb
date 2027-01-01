# The same question with the method's name or the class held in a variable:
# a reopened builtin module's visibility word answers for the classes under it.

module Enumerable
  private :min_by
  undef_method :each_cons
  def added = 1
end
module Comparable; protected :clamp; end

class Table < Hash; end
class Bag
  include Enumerable
  def each = yield(1)
end

%i[min_by max_by each_cons added].each do |name|
  p [name, Hash.method_defined?(name), Hash.private_method_defined?(name), Hash.method_defined?(name, false)]
  p [name, Table.method_defined?(name), Bag.method_defined?(name), Bag.private_method_defined?(name)]
end
[Hash, Array, Range, Table, Bag].each { |k| p [k, k.method_defined?(:min_by), k.private_method_defined?(:min_by)] }
[String, Integer, Time, Hash].each { |k| p [k, k.public_method_defined?(:clamp), k.protected_method_defined?(:clamp)] }

# Array has a map of its own ahead of the module; Complex undefines clamp
module Enumerable; private :map; end
class Row < Array; include Enumerable; end
%i[map min_by max_by].each { |name| p [name, Row.method_defined?(name), Row.private_method_defined?(name)] }
[Complex, Rational].each { |k| p [k, k.method_defined?(:clamp), k.protected_method_defined?(:clamp)] }

# ...also where the program reopens the builtin to include the module again; Set has a to_set of its own
module Enumerable; private :to_set; end
class Array; include Enumerable; end
class Integer; include Comparable; end
class Row2 < Array; end
class Tags < Set; end
%i[map min_by to_set].each do |name|
  [Array, Row, Row2, Set, Tags].each do |k|
    next if name == :map && k <= Set
    p [name, k, k.method_defined?(name), k.private_method_defined?(name)]
  end
end
p Set.method_defined?(:to_set), Tags.new.respond_to?(:to_set), Tags.new.respond_to?(:min_by)
p %i[clamp <].map { |name| [Integer.method_defined?(name), Integer.protected_method_defined?(name)] }
