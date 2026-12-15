# flat_map (and collect_concat) on a receiver known only at run time: a
# local written nil, then an Array filled in a block's rescue, as Active
# Support's notification fanout collects its subscribers' exceptions. The
# boxed receiver took the Hash face's flat_map and raised NoMethodError for
# the Array it holds.
class GroupError < StandardError
  attr_reader :exceptions
  def initialize(exceptions)
    @exceptions = exceptions
    super("#{exceptions.size} errors")
  end
end

def guard(collection)
  exceptions = nil
  collection.each do |s|
    yield s
  rescue Exception => e
    exceptions ||= []
    exceptions << e
  end
  if exceptions
    exceptions = exceptions.flat_map do |exception|
      exception.is_a?(GroupError) ? exception.exceptions : [exception]
    end
    raise exceptions.first if exceptions.size == 1
    raise GroupError.new(exceptions), cause: exceptions.first
  end
end

begin
  guard([1, 2]) { |x| raise ArgumentError, "bad #{x}" if x == 2 }
rescue => e
  p [e.class, e.message]
end
begin
  guard([1, 2]) { |x| raise ArgumentError, "bad #{x}" }
rescue => e
  p [e.class, e.message, e.exceptions.map(&:message)]
end

# a block value that is no Array is taken as it is, one level only, and an
# empty block gives nil per element
ex = nil
ex ||= []
ex << 1 << [2, [3]] << "s"
p ex.flat_map { |x| x }
p ex.collect_concat { |x| [x, x] }
p ex.flat_map { }

# a Hash held boxed still flat-maps its pairs
h = nil
h ||= {}
h[:a] = 1
p h.flat_map { |k, v| [k, v] }
