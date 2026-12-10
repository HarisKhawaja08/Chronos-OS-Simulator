// utils/Json.h — tiny dependency-free pretty-printing JSON writer.
#pragma once

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

class JsonWriter
{
public:
    JsonWriter& beginObject() { return open('{'); }
    JsonWriter& endObject() { return close('}'); }
    JsonWriter& beginArray() { return open('['); }
    JsonWriter& endArray() { return close(']'); }

    JsonWriter& key(const std::string& k)
    {
        separator();
        os_ << '"' << escape(k) << "\": ";
        afterKey_ = true;
        return *this;
    }

    JsonWriter& value(const std::string& s) { separator(); os_ << '"' << escape(s) << '"'; return *this; }
    JsonWriter& value(const char* s) { return value(std::string(s)); }
    JsonWriter& value(bool b) { separator(); os_ << (b ? "true" : "false"); return *this; }
    JsonWriter& value(int v) { separator(); os_ << v; return *this; }
    JsonWriter& value(long v) { separator(); os_ << v; return *this; }
    JsonWriter& value(double v)
    {
        separator();
        os_ << std::fixed << std::setprecision(4) << (std::isfinite(v) ? v : 0.0);
        os_.unsetf(std::ios::floatfield);
        return *this;
    }
    JsonWriter& inlineInts(const std::vector<int>& v)
    {
        separator();
        os_ << '[';
        for (std::size_t i = 0; i < v.size(); ++i) os_ << (i ? "," : "") << v[i];
        os_ << ']';
        return *this;
    }

    template <typename T> JsonWriter& field(const std::string& k, const T& v) { return key(k).value(v); }

    std::string str() const { return os_.str() + "\n"; }

private:
    JsonWriter& open(char c)
    {
        separator();
        os_ << c;
        first_.push_back(true);
        return *this;
    }
    JsonWriter& close(char c)
    {
        const bool empty = first_.back();
        first_.pop_back();
        if (!empty) newline();
        os_ << c;
        return *this;
    }
    void separator()
    {
        if (afterKey_) { afterKey_ = false; return; }
        if (first_.empty()) return;
        if (!first_.back()) os_ << ',';
        first_.back() = false;
        newline();
    }
    void newline() { os_ << '\n' << std::string(first_.size() * 2, ' '); }

    static std::string escape(const std::string& s)
    {
        std::string out;
        for (char c : s)
        {
            switch (c)
            {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20) out += ' ';
                    else out += c;
            }
        }
        return out;
    }

    std::ostringstream os_;
    std::vector<bool> first_;
    bool afterKey_ = false;
};
