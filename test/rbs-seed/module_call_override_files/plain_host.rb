require_relative "shared_label"
class McfPlain
  include McfShared
  def mcf_one
    mcf_tagged(1)
  end
end
