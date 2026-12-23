class Ledger
  @@n = 7
  @@items = [1]
  @@text = "a"

  def self.run
    @@n += (p :right; @@n = 100; 1)
    p @@n
    begin
      p (@@items += (p :array; GC.start; self.freeze; [2]))
    rescue => e
      p e.class
    end
    p @@items
    begin
      @@n += (p :divide; 1 / 0)
    rescue => e
      p e.class
    end
    begin
      @@text += (p :string; "b")
    rescue => e
      p e.class
    end
    p @@n
    p @@text
  end
end
Ledger.run
class Unset
  @@n = 1 unless ARGV.empty?

  def self.run
    begin
      @@n += (p :skipped; 2)
    rescue NameError => e
      p e.name
    end
    p defined?(@@n)
  end
end
Unset.run
class Optional
  @@n = ARGV.empty? ? nil : 1

  def self.run
    self.freeze
    begin
      @@n += (p :right; 1 / 0)
    rescue => e
      p e.class
    end
    p @@n
  end
end
Optional.run
