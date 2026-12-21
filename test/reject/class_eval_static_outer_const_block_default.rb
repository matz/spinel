# The loop's block has an optional parameter whose default runs with the
# block: the graft would drop it. Not grafted.
module Web
  NAMES = [:a].freeze
  class Conn
    NAMES.each { |m, unused = (puts "default evaluated")| class_eval "def #{m}; 1; end" }
  end
end
p Web::Conn.new.a
