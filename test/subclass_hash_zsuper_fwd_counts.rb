# A bare `super` from a `(...)` method into a builtin method passes what each call passed, a call with another count of
# arguments too.
module Wrap
  def fetch(...)
    super
  end
end

class Registry < Hash
  include Wrap
end

h = Registry.new
h[:a] = 1
p h.fetch(:a)
p h.fetch(:z, 9)
begin
  h.fetch
rescue ArgumentError => e
  puts e.message
end
p h.fetch(:q) { |k| [k, 1] }
