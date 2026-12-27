class AildSub < AildBase
  alias react deny
  alias secure? ssl?
  class << self
    alias kind other
  end
end
