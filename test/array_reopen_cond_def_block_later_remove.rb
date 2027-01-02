# A reopened Array's conditional def that ran, beside a subclass's own def,
# and a later remove_method of the name: calls before the removal run the
# reopened def, with or without a block.
class Array
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "on"
    def map = :own
    def index = :own
  end
end
class Sub < Array
  def map = :sub
  def index = :sub
end
p [1, 2].map { |x| x * 10 }
p [1, 2].index
p [1, 2].index { |x| x > 1 }
class Array
  remove_method :map
  remove_method :index
end
p [1, 2].map { |x| x * 10 }
