class E1 < StandardError
  include Comparable
end
class E2 < E1; end
p E1 <= Comparable
p E2 <= Comparable
p E2.new.kind_of?(Comparable)
begin
  raise E2
rescue Comparable
  p :comparable
rescue StandardError
  p :standard
end
class E3 < StandardError
  prepend Enumerable
end
p E3.new.kind_of?(Enumerable)
p E3.new.is_a?(Comparable)
p E2.new.instance_of?(Comparable)
