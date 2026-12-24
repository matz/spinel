module Regexp::Syntax
  module Token; All = :builtin; end
end
module Lib
  module Regexp; module Syntax; module Token; All = :lib; end; end; end
end
class User
  include Lib
  def self.read = Regexp::Syntax::Token::All
end
p User.read
