module McfEarlier
  include McfShared
  def mcf_tagged(value)
    "earlier " + value.to_s
  end
end
