module Kit
  class Token < Base
    include Opts
    option :size
    also :count, :size
    fixed :color, "red"
    constant :LIMIT, 7
    limit 5
  end
end
