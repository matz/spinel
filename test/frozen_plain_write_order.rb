class Register
  @@n = 1

  def run
    @name = "old"
    begin
      p (@name = (p :right; self.freeze; "new"))
    rescue => e
      p e.class
    end
    p @name
    begin
      @name = (p :divide; 1 / 0; "ignored")
    rescue => e
      p e.class
    end
  end

  def self.run
    @n = 2
    begin
      @@n = (p :class_variable; self.freeze; 3)
    rescue => e
      p e.class
    end
    begin
      p (@n = (p :field; 4))
    rescue => e
      p e.class
    end
    begin
      @@n = nil.missing
    rescue => e
      p e.class
    end
    p @@n
    p @n
  end
end
Register.new.run
Register.run
class Chain
  def run
    self.freeze unless ARGV.empty?
    @a = @b = (p :once; 1)
    p @a, @b
    @rows = Array.new(2) { |i| [i] }
    p @rows[1][0]
    self.freeze
    begin
      @a = nil.missing
    rescue => e
      p e.class
    end
  end
end
Chain.new.run

# A nil chain clears each slot in its own representation. Inner assignments
# still take effect when the receiver rejects the outer write.
class Ledger
  def clear
    @name = "old"
    @count = 9
    p (@name = @count = nil)
    p @name, @count
    @count = 3
    p (@count = @name = nil)
    @name = "kept"
    value = 42
    self.freeze
    begin
      @name = value = nil
    rescue FrozenError
      p value, @name
    end
  end
end
Ledger.new.clear
