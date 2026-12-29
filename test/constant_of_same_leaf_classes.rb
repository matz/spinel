# A constant written on two branches with classes of one leaf name in two
# modules: the class is the one of the branch that ran, not the last write's.
module Client
  module Ext
    class Connection
      def kind = :ext
    end
  end
  module Pure
    class Connection
      def kind = :pure
    end
  end
  if ARGV.empty?
    Connection = Ext::Connection
  else
    Connection = Pure::Connection
  end
  Other = Ext::Connection
  Other2 = ARGV.empty? ? Pure::Connection : Ext::Connection
end

c = Client::Connection.new
p c.kind, Client::Connection, c.is_a?(Client::Ext::Connection)
p Client::Other.new.kind, Client::Other2.new.kind
