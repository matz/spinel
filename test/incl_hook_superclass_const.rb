module Ext; def self.included(b) = puts("top Ext #{b}"); end
class Base
  module Ext; def self.included(b) = puts("Base::Ext #{b}"); end
end
class Sub < Base; include Ext; end
