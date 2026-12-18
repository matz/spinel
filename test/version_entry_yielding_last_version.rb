# A constructor whose initialize version is known only at run time goes
# through the version entry, and the last version yields with a default that
# reads self, so no splice of it runs: the entry's arm calls its proc-form
# clone.

# Every version yields: the entry is spliced into each `new`, and its arm
# hands the clone the block of the `new` it is spliced into (a forwarded one,
# a proc, or none)
class R
  def initialize(a, b = self.class)
    @a = a
    yield self if block_given?
  end
  attr_reader :a
  def self.make(x) = new(x)
  def self.make_b(x, &blk) = new(x, &blk)
end
p R.make(1).a
class R
  def initialize(a, b = self.class)
    @a = a + 10
    yield self if block_given?
  end
end
p R.make(2).a
pr = proc { |r| p [:pr, r.a] }
p R.new(3, &pr).a
p R.make_b(4) { |r| p [:blk, r.a] }.a
p R.make_b(5).a

# The first version takes the block as a proc: the entry is a function of
# its own, and its arm calls the last version's clone with that proc
class S
  def initialize(a, b = nil, &k)
    @a = a
  end
  attr_reader :a
  def self.make(x, &blk)
    new(x, &blk)
    nil
  end
  def self.made(x, &blk) = new(x, &blk).a
end
S.make(1)
p S.made(2)
class S
  def initialize(a, b = self.class)
    @a = a + 10
    yield self if block_given?
  end
end
S.make(3) { |s| p [:sblk, s.a] }
p S.made(4) { |s| p [:sblk, s.a] }
p S.made(5)

# a method of the program spelled as the entry's clone is in C keeps apart
class R
  def initialize_entry_pf = :own
  def initialize_entry = :own_entry
end
p R.make(6).initialize_entry_pf
p R.make(7).initialize_entry
