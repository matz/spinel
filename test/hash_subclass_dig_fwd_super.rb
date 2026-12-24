class H < Hash
  def dig(key, ...)
    key = key.to_s
    super
  end
end
h = H.new
h["n"] = {"m" => 2}
p h.dig(:n, "m")
