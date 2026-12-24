module Outer
  module Ext; def self.included(b) = puts("Outer::Ext #{b}"); end
end
E = Outer::Ext
class A; include E; end
