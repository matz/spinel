# A Hash subclass includes Enumerable through Hash, whatever other classes
# of the program include, conditionally or not.
class List < Array
  include Enumerable unless ARGV.any?
end
class Base
  include Comparable
end
class Tbl < Hash
end
class Tbl2 < Hash
  include Enumerable
end
p Tbl.include?(Enumerable)
p Tbl2.include?(Enumerable)
p Tbl < Enumerable
p Tbl.include?(Comparable)
p Base.include?(Enumerable)
p List.include?(Enumerable)
