# define_singleton_method(:HTML, Doc.method(:HTML4)) in a module, beside a module with a bare module_function: the copy
# is made, for a call written `Doc::HTML(x)` too.
module Doc
  module Helper
    module_function

    def clean(s) = s.strip

    def twice(s) = clean(s) * 2
  end

  class << self
    def HTML4(...)
      Doc::HTML4::Page.parse(...)
    end
  end

  module HTML4
    class Page
      attr_reader :text

      def initialize(text, url) = (@text = text; @url = url)

      def self.parse(input, url = nil)
        page = new(Doc::Helper.twice(input), url)
        yield page if block_given?
        page
      end
    end
  end

  HTML = Doc::HTML4
  define_singleton_method(:HTML, Doc.method(:HTML4))
end

module Doc
  class Test
    def with_colons = Doc::HTML(" a ").text

    def with_dot = Doc.HTML(" b ", "url") { |page| p page.text }.text
  end
end

p Doc::Test.new.with_colons
p Doc::Test.new.with_dot
p Doc::HTML == Doc::HTML4
