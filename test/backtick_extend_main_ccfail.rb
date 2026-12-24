module M
  def `(c) = c.size
end
extend M
p `echo hi`
