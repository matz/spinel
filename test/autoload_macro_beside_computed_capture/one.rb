require_relative "text"
class One < Base
  default_options b: 2, c: nil
  def self.token(session, path: nil, method: :post)
  end
end
