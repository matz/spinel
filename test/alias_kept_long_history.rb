def keep(&block) = block
# More versions than the dispatch arm budget, but a single possible
# source after the undef. Each def must have its own syntax node.
class K
  def self.foo = 0; def self.foo = 1; def self.foo = 2; def self.foo = 3; def self.foo = 4
  def self.foo = 5; def self.foo = 6; def self.foo = 7; def self.foo = 8; def self.foo = 9
  def self.foo = 10; def self.foo = 11; def self.foo = 12; def self.foo = 13; def self.foo = 14
  def self.foo = 15; def self.foo = 16; def self.foo = 17; def self.foo = 18; def self.foo = 19
  def self.foo = 20; def self.foo = 21; def self.foo = 22; def self.foo = 23; def self.foo = 24
  def self.foo = 25; def self.foo = 26; def self.foo = 27; def self.foo = 28; def self.foo = 29
  def self.foo = 30; def self.foo = 31; def self.foo = 32; def self.foo = 33; def self.foo = 34
  def self.foo = 35; def self.foo = 36; def self.foo = 37; def self.foo = 38; def self.foo = 39
  def self.foo = 40; def self.foo = 41; def self.foo = 42; def self.foo = 43; def self.foo = 44
  def self.foo = 45; def self.foo = 46; def self.foo = 47; def self.foo = 48; def self.foo = 49
  def self.foo = 50; def self.foo = 51; def self.foo = 52; def self.foo = 53; def self.foo = 54
  def self.foo = 55; def self.foo = 56; def self.foo = 57; def self.foo = 58; def self.foo = 59
  def self.foo = 60; def self.foo = 61; def self.foo = 62; def self.foo = 63; def self.foo = 64
  class << self
    undef foo
    $pending = keep { alias saved foo }
  end
end
begin
  $pending.call
rescue NameError => e
  p e.name
end
def K.foo = :new
$pending.call
p K.saved
