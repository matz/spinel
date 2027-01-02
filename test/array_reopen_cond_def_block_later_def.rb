# A reopened Array's conditional def, a subclass's own def, and a later
# def or define_method of the name: each call runs the version in place
# at its time.
class Array
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "on"
    def map = :own
  end
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "off"
    def collect = :own
  end
end
class Sub < Array
  def map = :sub
  def collect = :sub
end
p [1, 2].map { |x| x * 10 }
p [1, 2].collect { |x| x * 10 }
class Array
  def map = :later
  define_method(:collect) { |&b| [:dm, b.call(1)] }
end
p [1, 2].map { |x| x * 10 }
p [1, 2].collect { |x| x * 10 }
p Sub.new.map
