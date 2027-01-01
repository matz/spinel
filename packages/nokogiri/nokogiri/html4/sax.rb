# frozen_string_literal: true

# spinel: HTML4::SAX, which require "nokogiri" leaves out, and the
# encoding detection HTML4 parsing of an IO uses (it reads the document
# with a SAX parser)
require_relative "../xml/sax"
require_relative "encoding_reader"
require_relative "sax/parser_context"
require_relative "sax/parser"
require_relative "sax/push_parser"
