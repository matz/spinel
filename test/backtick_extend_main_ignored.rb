module M
  def `(c) = "M #{c}"
end
extend M
p `echo hi`
