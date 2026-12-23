%% The document's and an iframe's permissions policy as a script reads it (src/script/policy.c).
area(policy).

interface('Document', [featurePolicy = same]).
interface('HTMLIFrameElement', [featurePolicy = same]).
interface('PermissionsPolicy', [allowedFeatures, allowsFeature, features, getAllowlistForFeature]).

%% an iframe's: its element
hidden([policy_of]).
