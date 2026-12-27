module Doc
  module Tools
    def tool = "tool"
  end
  module Conv
    autoload :Base, "#{__dir__}/conv/base"
    autoload :Doc, "#{__dir__}/conv/doc"
    extend ::Doc::Tools
  end
end
