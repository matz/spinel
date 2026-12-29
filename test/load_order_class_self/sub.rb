class LocsSub < LocsBase
  alias secure? ssl?
  alias react deny
  class << self
    alias kind other
  end
end
