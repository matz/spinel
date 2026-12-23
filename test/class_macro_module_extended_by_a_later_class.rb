# Two classes extend one macro module by its path, in a program that loads
# json. The first class's macro calls are expanded while the walk has not
# reached the second's `extend App::Model::Macros`, whose path names a module
# of the program's all the same: json's own `load` stays what its load_file
# calls, and no call here may define a method unseen.
require "json"

module App
  module Model
    class Schema
      attr_reader :columns

      def initialize
        @columns = []
      end

      def declare(column, type)
        @columns << "#{column}:#{type}"
      end
    end

    module Macros
      def attribute(name, type)
        declare_attribute(name.to_s, type)
        define_method(name) { "#{name} of #{self.class.name}" }
      end

      def belongs_to(name)
        attribute "#{name}_id", :integer
        define_method(name) { name.to_s }
      end
    end

    class Base
      def self.schema = (@schema ||= Schema.new)
      def self.declare_attribute(column, type) = schema.declare(column, type)
    end
  end
end

class Post < App::Model::Base
  extend App::Model::Macros
  attribute :title, :string
  belongs_to :author
end

class Comment < App::Model::Base
  extend App::Model::Macros
  attribute :body, :string
  belongs_to :post
end

p Post.schema.columns, Comment.schema.columns
p Post.new.title, Post.new.author, Post.new.author_id
p Comment.new.body, Comment.new.post, Comment.new.post_id
puts JSON.generate({ "columns" => Post.schema.columns })
