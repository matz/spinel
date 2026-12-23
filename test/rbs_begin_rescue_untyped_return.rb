module G
  def self.c(v)
    begin
      v
    rescue
      [1]
    end
  end
  def self.g(v)
    r = nil
    r = v
    r
  end
end
p G.c(["z"])
p G.g(["z"])
