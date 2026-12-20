class Ledger
  @@n = 8
  @@memo = nil
  @@log = ["old"]

  def self.run
    begin
      p (@@memo ||= (p :right; self.freeze; "new"))
    rescue => e
      p e.class
    end
    p @@memo
    p (@@n ||= (p :skip; 3))
    @@memo &&= (p :skip; "other")
    begin
      @@n &&= (p :divide; 1 / 0)
    rescue => e
      p e.class
    end
    begin
      @@log &&= (p :array; GC.start; ["changed"])
    rescue => e
      p e.class
    end
    p @@n
    p @@log
  end
end
Ledger.run
class Totals
  def self.run
    p (@@value ||= (p :first; 2r))
    p (@@value ||= (p :skip; 3r))
    self.freeze
    begin
      @@other ||= 4
    rescue => e
      p e.class
    end
    begin
      @@other &&= (p :skip; 5)
    rescue => e
      p e.class
    end
    p defined?(@@other)
    begin
      p @@other
    rescue => e
      p e.class
    end
  end
end
Totals.run
class Removed
  @@items = [1]
  remove_class_variable(:@@items)

  def self.run
    self.freeze
    begin
      p (@@items ||= (p :right; [2]))
    rescue => e
      p e.class
    end
    p defined?(@@items)
  end
end
Removed.run
class Restored
  @@n = 1

  def self.run
    @@n &&= (remove_class_variable(:@@n); 2)
    p defined?(@@n)
    p @@n
  end
end
Restored.run
class Entries
  def self.run
    @@items = ["old", 0]
    other = [1]
    source = ARGV.empty? ? other : [2]
    result = (@@items &&= source)
    @@items << "x"
    p result
    p source
  end
end
Entries.run
