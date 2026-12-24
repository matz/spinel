module Ext; def self.included(b) = puts("top Ext #{b}"); end
module Outer; end
module X
  module Outer::Ext; def self.included(b) = puts("Outer::Ext #{b}"); end
end
class A; include Outer::Ext; end
