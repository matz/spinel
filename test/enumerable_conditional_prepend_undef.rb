class C
  include Enumerable
  undef reduce
  def run
    reduce()
  rescue StandardError => e
    p e.class
  end
end
module M
  include Enumerable
end
c = C.new
c.run
class C
  prepend M if ARGV.empty?
end
c.run
module M
  undef reduce
end
c.run

# The same module's undef has no effect on a skipped prepend.
class Plain
  include Enumerable
  prepend M unless ARGV.empty?
  def run
    reduce()
  rescue StandardError => e
    p e.class
  end
end
Plain.new.run
