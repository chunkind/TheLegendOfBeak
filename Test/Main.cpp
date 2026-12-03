#include <iostream>
#include <string>
#include <vector>

using namespace std;

int t;
string p, s;

vector<string> split(const string& input, const string& deli)
{
	vector<string> v;
	int start = 0;
	int end = input.find(deli);
	while (end != string::npos)
	{
		v.push_back(input.substr(start, end));
		start = end + deli.size();
		end = input.find(deli, start);
	}
	v.push_back(input.substr(start));
	return v;
}

bool check(string s, string f, string l)
{
	for (int i = 0; i < f.length(); i++)
	{
		if (s[i] != f[i])
			return false;
	}

	for (int i = l.length()-1; i >= 0; i--)
	{
		if (s[i] != f[i])
			return false;
	}

	return true;
}

int main()
{
	ios_base::sync_with_stdio(false);
	cin.tie(nullptr);

	cin >> t;
	cin >> p;
	vector<string> spt = split(p, "*");
	while (t--)
	{
		cin >> s;
		bool r = check(s, spt[0], spt[1]);
		if (r)
			cout << "DA" << '\n';
		else
			cout << "NE" << '\n';
	}


	return 0;
}