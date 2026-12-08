module Ace
  autoload :Store, "ace/store"
  def self.store = Store.new.kind
end
