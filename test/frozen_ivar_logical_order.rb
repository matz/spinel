class Entry
  def run
    @n = 8
    begin
      @n &&= (p :right; @n = nil; freeze; 3)
    rescue => e
      p e.class
    end
    p @n
    p (@n &&= (p :skip; 4))
    begin
      @n ||= (p :divide; 1 / 0)
    rescue => e
      p e.class
    end
    p @n
  end
end
Entry.new.run

class Store
  def self.run
    @n = 7
    @memo = nil
    begin
      @memo ||= (p :fill; self.freeze; "added")
    rescue => e
      p e.class
    end
    p @memo
    p (@n ||= (p :skip; 9))
    begin
      p (@n &&= (p :replace; 3))
    rescue => e
      p e.class
    end
    p @n
  end
end
Store.run
