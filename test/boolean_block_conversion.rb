class TrueClass
  def to_proc
    proc {}
  end
end

class Target
  def self.call
    p :unexpected
  end
end

begin
  Target.call(&(p :argument; false))
rescue => e
  p e.class
end

begin
  Target&.call(&false)
rescue => e
  p e.class
end
target = ARGV.empty? ? nil : Target
p target&.call(&(p :skipped; false))
nil&.call(&(p :skipped; true))
nil&.call(p(:skipped), &(p :skipped; true))
p nil&.freeze(p(:skipped), &(p :skipped; x = 1; nil))
p x
