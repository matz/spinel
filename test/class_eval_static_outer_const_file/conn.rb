module Web
  class Conn
    NAMES.each do |m|
      class_eval "def #{m} = :#{m}", __FILE__, __LINE__
    end
  end
end
