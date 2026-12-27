# ripper.rb -- Ripper over the Prism of the build.
#
# Prism has CRuby's Ripper in Ruby (Prism::Translation::Ripper), with the
# trees of sexp and the tokens of lex. Its files warn under -w, so the
# warnings are off while they load.

verbose, $VERBOSE = $VERBOSE, nil
begin
  require "prism"
  require "prism/translation/ripper"
ensure
  $VERBOSE = verbose
end

Ripper = Prism::Translation::Ripper

# CRuby's Ripper takes a String, an object with to_str or an IO; Prism takes a String.
module Ripper::AnySource
  def self.text(src)
    return src if src.is_a?(String)
    return src.to_str if src.respond_to?(:to_str)
    return src.read if src.respond_to?(:read)
    return src.gets(nil) || "" if src.respond_to?(:gets)

    name = src.nil? ? "nil" : src.class
    raise TypeError, "no implicit conversion of #{name} into String"
  end

  %i[parse sexp sexp_raw].each do |name|
    define_method(name) do |src, *args, **options|
      super(Ripper::AnySource.text(src), *args, **options)
    end
  end

  # Prism's tokens delegate to an Array; CRuby's lex answers the Arrays.
  def lex(src, *args, **options) = super(Ripper::AnySource.text(src), *args, **options).map(&:to_a)
  def tokenize(...) = lex(...).map { |token| token[2] }

  # Ripper.new and that of a subclass
  module Instance
    def initialize(src, *args) = super(Ripper::AnySource.text(src), *args)
  end
end
Ripper.singleton_class.prepend(Ripper::AnySource)
Ripper.prepend(Ripper::AnySource::Instance)
