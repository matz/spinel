# spinel: not-cruby: CRuby snapshots the replacement. Spinel raises at the alias when a callback may have changed its source.
class Changed
  def other = :new
  def self.replace
    puts :replace
    alias_method :pick, :other
    true
  end

  def self.choose
    action = :replace
    [self].each(&action)
    puts :predicate
    true
  end

  def original = :old
  alias pick original
  alias saved pick if choose
end

p Changed.new.saved
